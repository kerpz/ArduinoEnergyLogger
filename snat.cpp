// SNAT Megatec / RS232
#include <SoftwareSerial.h>
SoftwareSerial mtSerial(D5, D6); // RX, TX

uint16_t megatec_error = 0;
bool snat_data_valid = false;
float inv_in_voltage;
float inv_in_fault_voltage;
float inv_out_voltage;
float inv_out_power;
float inv_in_frequency;
float inv_temperature;
float inv_cell_voltage;
char inv_flags[9] = "";

namespace {
struct SnatReading
{
  float input, fault, output, power, frequency, cell, temperature;
  char flags[9];
};

// Parse only within a fixed field; never pass wire data to C string functions.
constexpr bool snatNumber(const char *data, size_t start, size_t width, float &value)
{
  size_t end = start + width;
  while (start < end && data[start] == ' ') ++start;
  while (end > start && data[end - 1] == ' ') --end;
  if (start == end) return false;
  float parsed = 0.0f;
  float scale = 1.0f;
  bool decimal = false;
  bool digit = false;
  bool fractionDigit = false;
  for (size_t i = start; i < end; ++i)
  {
    const char c = data[i];
    if (c == '.' && !decimal)
    {
      decimal = true;
      continue;
    }
    if (c < '0' || c > '9') return false;
    digit = true;
    if (decimal)
    {
      scale *= 0.1f;
      parsed += (c - '0') * scale;
      fractionDigit = true;
    }
    else
      parsed = parsed * 10.0f + c - '0';
  }
  if (!digit || (decimal && !fractionDigit)) return false;
  value = parsed;
  return true;
}

constexpr bool parseSnatResponse(const char *data, size_t length, SnatReading &reading)
{
  if (!data || length != 47 || data[0] != '(' || data[46] != '\r')
    return false;
  constexpr size_t separators[] = {6, 12, 18, 22, 27, 32, 37};
  for (size_t position : separators)
    if (data[position] != ' ') return false;

  SnatReading parsed{};
  if (!snatNumber(data, 1, 5, parsed.input) ||
      !snatNumber(data, 7, 5, parsed.fault) ||
      !snatNumber(data, 13, 5, parsed.output) ||
      !snatNumber(data, 19, 3, parsed.power) ||
      !snatNumber(data, 23, 4, parsed.frequency) ||
      !snatNumber(data, 28, 4, parsed.cell) ||
      !snatNumber(data, 33, 4, parsed.temperature))
    return false;
  for (size_t i = 0; i < 8; ++i)
  {
    if (data[38 + i] != '0' && data[38 + i] != '1') return false;
    parsed.flags[i] = data[38 + i];
  }
  parsed.flags[8] = '\0';
  parsed.power *= 10.0f; // Preserve the existing inverter load-to-watts conversion.
  reading = parsed;
  return true;
}
}

void snatSetup()
{
  mtSerial.begin(2400);
}

void snatLoop()
{
  constexpr size_t responseLength = 47;
  char data[responseLength + 1] = {};
  size_t received = 0;
  mtSerial.listen();
  while (mtSerial.available()) mtSerial.read();
  mtSerial.write('Q');
  mtSerial.write('1');
  mtSerial.write('\r');

  const uint32_t startedAt = millis();
  while (received < responseLength && millis() - startedAt < 225)
  {
    if (mtSerial.available()) data[received++] = mtSerial.read();
    delay(1);
  }

  SnatReading reading{};
  snat_data_valid = parseSnatResponse(data, received, reading);
  if (!snat_data_valid)
  {
    if (megatec_error < UINT16_MAX) ++megatec_error;
    return;
  }
  inv_in_voltage = reading.input;
  inv_in_fault_voltage = reading.fault;
  inv_out_voltage = reading.output;
  inv_out_power = reading.power;
  inv_in_frequency = reading.frequency;
  inv_cell_voltage = reading.cell;
  inv_temperature = reading.temperature;
  for (size_t i = 0; i < sizeof(inv_flags); ++i)
    inv_flags[i] = reading.flags[i];
}
