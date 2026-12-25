#include <ESP8266WebServer.h>
#include <ArduinoJson.h>
#include <math.h>
#include <stdlib.h>

#include "webserver.h"

ESP8266WebServer webServer(80);

namespace {
bool uploadAllowed = false;
bool uploadStarted = false;
bool uploadSucceeded = false;

JsonArray addGroup(JsonArray groups, const char *label, const char *name, uint8_t expanded = 1)
{
  JsonObject group = groups.createNestedObject();
  group["label"] = label;
  group["name"] = name;
  group["value"] = expanded;
  return group.createNestedArray("elements");
}

void addText(JsonArray elements, const char *label, const char *name,
             const String &value, bool disabled = false, bool password = false)
{
  JsonObject item = elements.createNestedObject();
  item["type"] = password ? "password" : "text";
  item["label"] = label;
  item["name"] = name;
  item["value"] = value;
  if (disabled) item["attrib"] = "disabled";
}

void addAlert(JsonArray elements, const String &message)
{
  JsonObject item = elements.createNestedObject();
  item["type"] = "alert";
  item["value"] = message;
}

void addButton(JsonArray elements, const char *label, const char *name, const char *confirm = nullptr)
{
  JsonObject item = elements.createNestedObject();
  item["type"] = "button";
  item["label"] = label;
  item["name"] = name;
  item["value"] = name;
  if (confirm) item["confirm"] = confirm;
}

void addToggle(JsonArray elements, const char *label, const char *name, uint8_t value)
{
  JsonObject item = elements.createNestedObject();
  item["type"] = "select";
  item["label"] = label;
  item["name"] = name;
  item["value"] = String(value ? 1 : 0);
  JsonArray options = item.createNestedArray("options");
  JsonArray off = options.createNestedArray();
  off.add("0"); off.add("Disabled");
  JsonArray on = options.createNestedArray();
  on.add("1"); on.add("Enabled");
}

void sendAlert(int status, const String &message)
{
  DynamicJsonDocument doc(768);
  addAlert(addGroup(doc.to<JsonArray>(), "Message", "message"), message);
  String json;
  serializeJson(doc, json);
  webServer.send(status, "application/json", json);
}

void sendDocument(DynamicJsonDocument &doc, int status = 200)
{
  if (doc.overflowed())
  {
    sendAlert(500, "Not enough memory to build the response.");
    return;
  }
  String json;
  serializeJson(doc, json);
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send(status, "application/json", json);
}

bool sameOrigin()
{
  const String origin = webServer.header("Origin");
  return origin.length() == 0 || origin == "http://" + webServer.hostHeader();
}

bool allowRequest()
{
  if (webServer.method() == HTTP_POST && !sameOrigin())
  {
    sendAlert(403, "Request origin does not match this device.");
    return false;
  }
  return true;
}

bool parseRequest(DynamicJsonDocument &doc)
{
  const String body = webServer.arg("plain");
  const DeserializationError error = deserializeJson(doc, body.length() ? body : "{}");
  if (error || !doc.is<JsonObject>())
  {
    sendAlert(400, "Invalid configuration JSON; settings were not saved.");
    return false;
  }
  return true;
}

uint8_t expanded(JsonObjectConst input, const char *name, uint8_t fallback)
{
  return input.containsKey(name) ? input[name].as<uint8_t>() != 0 : fallback;
}

int signalQuality(int rssi)
{
  return rssi <= -100 ? 0 : rssi >= -50 ? 100 : 2 * (rssi + 100);
}

bool numberValue(JsonVariantConst value, double &number)
{
  if (value.is<const char *>())
  {
    const char *text = value.as<const char *>();
    if (value.as<JsonString>().size() != strlen(text)) return false;
    char *end = nullptr;
    number = strtod(text, &end);
    if (end == text) return false;
    while (*end == ' ' || *end == '\t') ++end;
    if (*end) return false;
  }
  else if (value.is<double>())
    number = value.as<double>();
  else
    return false;
  return isfinite(number);
}

bool updateConfig(JsonObjectConst input)
{
  struct StringField { const char *name; char *destination; size_t capacity; };
  const StringField strings[] = {
    {"ap_ssid", ap_ssid, sizeof(ap_ssid)}, {"ap_key", ap_key, sizeof(ap_key)},
    {"sta_ssid", sta_ssid, sizeof(sta_ssid)}, {"sta_key", sta_key, sizeof(sta_key)},
    {"api_url", api_url, sizeof(api_url)}, {"api_key", api_key, sizeof(api_key)}
  };
  bool changed = false;
  for (const StringField &field : strings)
  {
    if (!input.containsKey(field.name)) continue;
    JsonVariantConst value = input[field.name];
    if (!value.is<const char *>() || value.as<JsonString>().size() >= field.capacity ||
        value.as<JsonString>().size() != strlen(value.as<const char *>()))
    {
      sendAlert(400, "Invalid string or excessive length for " + String(field.name) + "; settings were not saved.");
      return false;
    }
    changed = true;
  }

  enum class NumberType { Byte, Word, Real };
  struct NumberField {
    const char *name;
    double minimum, maximum;
    NumberType type;
    void *destination;
  };
  const NumberField numbers[] = {
    {"sta_enable", 0, 1, NumberType::Byte, &sta_enable},
    {"beep_enable", 0, 1, NumberType::Byte, &beep_enable},
    {"analog_enable", 0, 1, NumberType::Byte, &analog_enable},
    {"display_enable", 0, 1, NumberType::Byte, &display_enable},
    {"ads1115_enable", 0, 1, NumberType::Byte, &ads1115_enable},
    {"post_enable", 0, 1, NumberType::Byte, &post_enable},
    {"ct_enable", 0, 1, NumberType::Byte, &ct_enable},
    {"ct_calibration", 0.0001, 10000, NumberType::Real, &ct_calibration},
    {"ct_voltage", 0.1, 1000, NumberType::Real, &ct_voltage},
    {"ct_pf", 0, 1, NumberType::Real, &ct_pf},
    {"srne_enable", 0, 1, NumberType::Byte, &srne_enable},
    {"snat_enable", 0, 1, NumberType::Byte, &snat_enable},
    {"http_timeout", 0, 60000, NumberType::Word, &http_timeout}
  };
  const auto readNumber = [](const NumberField &field) -> double {
    if (field.type == NumberType::Byte) return *static_cast<uint8_t *>(field.destination);
    if (field.type == NumberType::Word) return *static_cast<uint16_t *>(field.destination);
    return *static_cast<float *>(field.destination);
  };
  const auto writeNumber = [](const NumberField &field, double value) {
    if (field.type == NumberType::Byte) *static_cast<uint8_t *>(field.destination) = value;
    else if (field.type == NumberType::Word) *static_cast<uint16_t *>(field.destination) = value;
    else *static_cast<float *>(field.destination) = value;
  };
  constexpr size_t numberCount = sizeof(numbers) / sizeof(numbers[0]);
  double previousNumbers[numberCount];
  double nextNumbers[numberCount];
  for (size_t i = 0; i < numberCount; ++i)
  {
    const NumberField &field = numbers[i];
    previousNumbers[i] = nextNumbers[i] = readNumber(field);
    if (!input.containsKey(field.name)) continue;
    double value;
    if (!numberValue(input[field.name], value) || value < field.minimum ||
        value > field.maximum || (field.type != NumberType::Real && floor(value) != value))
    {
      sendAlert(400, "Invalid numeric value for " + String(field.name) + "; settings were not saved.");
      return false;
    }
    nextNumbers[i] = value;
    changed = true;
  }
  if (!changed) return true;

  // Retain runtime settings so a failed flash write is not applied silently.
  char previousStrings[sizeof(ap_ssid) + sizeof(ap_key) + sizeof(sta_ssid) +
                       sizeof(sta_key) + sizeof(api_url) + sizeof(api_key)];
  size_t offset = 0;
  for (const StringField &field : strings)
  {
    memcpy(previousStrings + offset, field.destination, field.capacity);
    offset += field.capacity;
    if (input.containsKey(field.name))
      strlcpy(field.destination, input[field.name].as<const char *>(), field.capacity);
  }
  for (size_t i = 0; i < numberCount; ++i)
    writeNumber(numbers[i], nextNumbers[i]);

  if (!saveConfig())
  {
    offset = 0;
    for (const StringField &field : strings)
    {
      memcpy(field.destination, previousStrings + offset, field.capacity);
      offset += field.capacity;
    }
    for (size_t i = 0; i < numberCount; ++i)
      writeNumber(numbers[i], previousNumbers[i]);
    sendAlert(500, "Storage write failed; previous runtime settings were restored.");
    return false;
  }
  return true;
}

void addFirmwareForm(JsonArray groups, const char *message = nullptr)
{
  JsonArray elements = addGroup(groups, "Firmware Upgrade", "firmware_upgrade");
  if (message) addAlert(elements, message);
  JsonObject file = elements.createNestedObject();
  file["type"] = "file"; file["label"] = "File"; file["name"] = "file";
  file["value"] = ""; file["accept"] = ".bin";
  addButton(elements, "UPLOAD", "upload");
}
} // namespace

void webserverSetup()
{
  webServer.collectHeaders("Origin");
  webServer.on("/", HTTP_GET, []() {
    if (!allowRequest()) return;
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send_P(200, PSTR("text/html"), index_html);
  });

  webServer.on("/system", HTTP_POST, []() {
    if (!allowRequest()) return;
    DynamicJsonDocument doc(8192);
    if (!parseRequest(doc)) return;
    JsonObjectConst input = doc.as<JsonObjectConst>();
    const uint8_t systemExpanded = expanded(input, "expand_system", 0);
    const uint8_t apExpanded = expanded(input, "expand_wifiap", 1);
    const uint8_t staExpanded = expanded(input, "expand_wifista", 1);
    const uint8_t commandExpanded = expanded(input, "expand_command", 1);
    if (input["reboot"] == "reboot")
    {
      sendAlert(200, "Rebooting.");
      delay(100);
      ESP.restart();
      return;
    }
    doc.clear();
    JsonArray groups = doc.to<JsonArray>();
    JsonArray system = addGroup(groups, "System", "expand_system", systemExpanded);
    addText(system, "Firmware", "firmware", APPNAME, true);
    addText(system, "Chip ID", "chip_id", String(ESP.getChipId()), true);
    addText(system, "Free Heap", "free_heap", String(ESP.getFreeHeap()), true);
    addText(system, "Flash ID", "flash_id", String(ESP.getFlashChipId()), true);
    addText(system, "Flash Size", "flash_size", String(ESP.getFlashChipSize()), true);
    time_t adjusted = epoch + timezone * 3600;
    struct tm *now = gmtime(&adjusted);
    char datetime[20] = "";
    if (now) strftime(datetime, sizeof(datetime), "%Y-%m-%d %H:%M:%S", now);
    addText(system, "System Date", "sys_date", datetime, true);
    JsonArray ap = addGroup(groups, "Wifi AP", "expand_wifiap", apExpanded);
    addText(ap, "AP MAC", "ap_mac", WiFi.softAPmacAddress(), true);
    addText(ap, "AP Address", "ap_address", WiFi.softAPIP().toString(), true);
    addText(ap, "AP SSID", "ap_ssid", ap_ssid, true);
    addText(ap, "Connected Devices", "connected_devices", String(WiFi.softAPgetStationNum()), true);
    JsonArray station = addGroup(groups, "Wifi Station", "expand_wifista", staExpanded);
    addText(station, "Status", "sta_status", WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected", true);
    addText(station, "MAC", "mac", WiFi.macAddress(), true);
    addText(station, "Address", "address", WiFi.localIP().toString(), true);
    addText(station, "SSID", "ssid", WiFi.SSID(), true);
    const int quality = WiFi.status() == WL_CONNECTED ? signalQuality(WiFi.RSSI()) : 0;
    addText(station, "Signal", "rssi", String(quality) + "%", true);
    addButton(addGroup(groups, "Command", "expand_command", commandExpanded),
              "REBOOT", "reboot", "Reboot the device?");
    sendDocument(doc);
  });

  webServer.on("/scan", HTTP_GET, []() {
    if (!allowRequest()) return;
    DynamicJsonDocument doc(8192);
    JsonArray networks = doc.to<JsonArray>();
    const int count = WiFi.scanComplete();
    if (count == WIFI_SCAN_FAILED)
      WiFi.scanNetworks(true);
    else if (count >= 0)
    {
      for (int i = 0; i < count && i < 32; ++i)
      {
        JsonObject entry = networks.createNestedObject();
        entry["rssi"] = WiFi.RSSI(i);
        entry["signal"] = signalQuality(WiFi.RSSI(i));
        entry["ssid"] = WiFi.SSID(i);
        entry["bssid"] = WiFi.BSSIDstr(i);
        entry["channel"] = WiFi.channel(i);
        entry["secure"] = WiFi.encryptionType(i);
        entry["hidden"] = WiFi.isHidden(i);
      }
      WiFi.scanDelete();
    }
    sendDocument(doc);
  });

  webServer.on("/config", HTTP_POST, []() {
    if (!allowRequest()) return;
    DynamicJsonDocument doc(8192);
    if (!parseRequest(doc) || !updateConfig(doc.as<JsonObjectConst>())) return;
    doc.clear();
    JsonArray groups = doc.to<JsonArray>();
    JsonArray ap = addGroup(groups, "Wifi AP", "expand_wifiap");
    addText(ap, "AP SSID", "ap_ssid", ap_ssid);
    addText(ap, "AP Key", "ap_key", ap_key, false, true);
    JsonArray station = addGroup(groups, "Wifi Sta", "expand_wifista");
    addToggle(station, "Wifi Sta", "sta_enable", sta_enable);
    JsonObject ssid = station.createNestedObject();
    ssid["type"] = "select"; ssid["label"] = "Sta SSID"; ssid["name"] = "sta_ssid";
    ssid["value"] = sta_ssid;
    JsonArray options = ssid.createNestedArray("options");
    JsonArray saved = options.createNestedArray(); saved.add(sta_ssid); saved.add(sta_ssid);
    const int count = WiFi.scanNetworks();
    for (int i = 0; i < count && i < 32; ++i)
    {
      if (WiFi.SSID(i) == sta_ssid) continue;
      JsonArray option = options.createNestedArray();
      option.add(WiFi.SSID(i));
      option.add(WiFi.SSID(i) + " " + String(signalQuality(WiFi.RSSI(i))) + "%");
    }
    WiFi.scanDelete();
    addText(station, "Sta Key", "sta_key", sta_key, false, true);
    JsonArray components = addGroup(groups, "Components", "expand_component");
    addToggle(components, "Beep", "beep_enable", beep_enable);
    addToggle(components, "Analog", "analog_enable", analog_enable);
    addToggle(components, "Display", "display_enable", display_enable);
    addToggle(components, "ADS1115", "ads1115_enable", ads1115_enable);
    addAlert(components, "Reboot after changing Wi-Fi or hardware settings.");
    JsonArray post = addGroup(groups, "Post", "expand_post");
    addToggle(post, "Post Enable", "post_enable", post_enable);
    addText(post, "API URL", "api_url", api_url);
    addText(post, "API Key", "api_key", api_key, false, true);
    addText(post, "HTTP Timeout (ms; 0 = 5000)", "http_timeout", String(http_timeout));
    JsonArray analog = addGroup(groups, "Analog", "expand_analog");
    addToggle(analog, "CT Enable", "ct_enable", ct_enable);
    addText(analog, "CT Voltage", "ct_voltage", String(ct_voltage, 2));
    addText(analog, "CT Calibration", "ct_calibration", String(ct_calibration, 4));
    addText(analog, "CT PF", "ct_pf", String(ct_pf, 4));
    addToggle(addGroup(groups, "SRNE", "expand_srne"), "SRNE Enable", "srne_enable", srne_enable);
    addToggle(addGroup(groups, "SNAT", "expand_snat"), "SNAT Enable", "snat_enable", snat_enable);
    addButton(addGroup(groups, "Page", "expand_page"), "UPDATE", "update");
    sendDocument(doc);
  });

  webServer.on("/app", HTTP_POST, []() {
    if (!allowRequest()) return;
    DynamicJsonDocument doc(8192);
    if (!parseRequest(doc)) return;
    JsonObjectConst input = doc.as<JsonObjectConst>();
    const uint8_t analogExpanded = expanded(input, "expand_analog", 1);
    const uint8_t srneExpanded = expanded(input, "expand_srne", 1);
    const uint8_t snatExpanded = expanded(input, "expand_snat", 0);
    const uint8_t errorsExpanded = expanded(input, "expand_errors", 0);
    const uint8_t pageExpanded = expanded(input, "expand_page", 0);
    uint8_t refresh = input.containsKey("refresh") ? input["refresh"].as<uint8_t>() : 2;
    if (refresh > 59) refresh = 59;
    doc.clear();
    JsonArray groups = doc.to<JsonArray>();
    if (analog_enable)
    {
      JsonArray analog = addGroup(groups, "Analog Sensor", "expand_analog", analogExpanded);
      addText(analog, "CT Voltage", "ct_voltage", String(ct_voltage, 2), true);
      addText(analog, "CT Current", "ct_current", String(ct_current, 3), true);
      addText(analog, "CT Power", "ct_power", String(ct_power, 2), true);
      addText(analog, "CT Energy (W min)", "ct_energy", String(ct_energy, 2), true);
    }
    if (srne_enable)
    {
      JsonArray srne = addGroup(groups, "SRNE Status", "expand_srne", srneExpanded);
      addText(srne, "Data Status", "srne_data_status", srne_data_valid ? "Valid" : "Unavailable", true);
      addText(srne, "Batt Voltage", "battery_voltage", String(battery_voltage, 2), true);
      addText(srne, "Batt Charge", "battery_charge", String(battery_charge, 2), true);
      addText(srne, "Batt Temperature", "battery_temperature", String(battery_temperature, 2), true);
      addText(srne, "MPPT Temperature", "mppt_temperature", String(mppt_temperature, 2), true);
      addText(srne, "PV Voltage", "pv_voltage", String(pv_voltage, 2), true);
      addText(srne, "PV Power", "pv_power", String(pv_power, 2), true);
      addText(srne, "PV Energy (W min)", "pv_energy", String(pv_energy, 2), true);
      addText(srne, "DC Voltage", "dc_voltage", String(dc_voltage, 2), true);
      addText(srne, "DC Power", "dc_power", String(dc_power, 2), true);
      addText(srne, "DC Energy (W min)", "dc_energy", String(dc_energy, 2), true);
    }
    if (snat_enable)
    {
      JsonArray snat = addGroup(groups, "SNAT Status", "expand_snat", snatExpanded);
      addText(snat, "Data Status", "snat_data_status", snat_data_valid ? "Valid" : "Unavailable", true);
      addText(snat, "Input Voltage", "inv_in_voltage", String(inv_in_voltage, 2), true);
      addText(snat, "Input Fault Voltage", "inv_in_fault_voltage", String(inv_in_fault_voltage, 2), true);
      addText(snat, "Output Voltage", "inv_out_voltage", String(inv_out_voltage, 2), true);
      addText(snat, "Out Power", "inv_out_power", String(inv_out_power, 2), true);
      addText(snat, "Output Energy (W min)", "inv_out_energy", String(inv_out_energy, 2), true);
      addText(snat, "Frequency", "inv_in_frequency", String(inv_in_frequency, 2), true);
      addText(snat, "Temperature", "inv_temperature", String(inv_temperature, 2), true);
      addText(snat, "Cell Voltage", "inv_cell_voltage", String(inv_cell_voltage, 2), true);
    }
    JsonArray errors = addGroup(groups, "Error", "expand_errors", errorsExpanded);
    if (srne_enable) addText(errors, "SRNE", "modbus_error", String(modbus_error), true);
    if (snat_enable) addText(errors, "SNAT", "megatec_error", String(megatec_error), true);
    addText(errors, "Wifi", "wifi_error", String(wifi_error), true);
    addText(errors, "Post", "post_error", String(post_error), true);
    JsonObject refreshItem = addGroup(groups, "Page", "expand_page", pageExpanded).createNestedObject();
    refreshItem["type"] = "refresh"; refreshItem["label"] = "Refresh";
    refreshItem["name"] = "refresh"; refreshItem["value"] = refresh;
    sendDocument(doc);
  });

  webServer.on("/firmware", HTTP_POST, []() {
    if (!allowRequest()) return;
    DynamicJsonDocument doc(1024);
    addFirmwareForm(doc.to<JsonArray>());
    sendDocument(doc);
  });
  webServer.on("/upload", HTTP_POST, []() {
    if (!allowRequest()) return;
    if (!uploadAllowed || !uploadSucceeded || Update.hasError())
    {
      sendAlert(500, "Upload failed; the device has not been restarted.");
      return;
    }
    sendAlert(200, "Upload complete; rebooting.");
    delay(100);
    ESP.restart();
  }, []() {
    HTTPUpload &upload = webServer.upload();
    if (upload.status == UPLOAD_FILE_START)
    {
      uploadAllowed = sameOrigin();
      uploadStarted = uploadSucceeded = false;
      if (!uploadAllowed) return;
      const uint32_t space = ESP.getFreeSketchSpace();
      if (space <= 0x1000) return;
      uploadStarted = Update.begin((space - 0x1000) & 0xfffff000);
    }
    else if (uploadAllowed && uploadStarted)
    {
      if (upload.status == UPLOAD_FILE_WRITE)
      {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
          Update.printError(Serial);
      }
      else if (upload.status == UPLOAD_FILE_END)
      {
        uploadSucceeded = Update.end(true);
        uploadStarted = false;
      }
      else if (upload.status == UPLOAD_FILE_ABORTED)
      {
        Update.end();
        uploadStarted = uploadSucceeded = false;
      }
    }
    yield();
  });

  webServer.onNotFound([]() {
    if (allowRequest()) sendAlert(404, "Page not found.");
  });
  Serial.print("Starting Webserver ... ");
  webServer.begin();
  Serial.println("Done");
}

void webserverLoop()
{
  webServer.handleClient();
}
